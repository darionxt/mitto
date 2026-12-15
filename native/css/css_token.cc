// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2009 Apple Inc. All rights reserved.
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2012 Apple Inc. All rights
// reserved.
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_token.h"

#include <array>
#include <numbers>

#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_parser_idioms.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

namespace {

struct UnitName {
  std::string_view name;
  CssUnit unit;
};

// Upstream: third_party/blink/renderer/core/css/css_primitive_value_units.json5
constexpr auto kUnitNames = std::to_array<UnitName>({
    {"em", CssUnit::kEms},
    {"ex", CssUnit::kExs},
    {"px", CssUnit::kPixels},
    {"cm", CssUnit::kCentimeters},
    {"mm", CssUnit::kMillimeters},
    {"q", CssUnit::kQuarterMillimeters},
    {"in", CssUnit::kInches},
    {"pt", CssUnit::kPoints},
    {"pc", CssUnit::kPicas},
    {"deg", CssUnit::kDegrees},
    {"rad", CssUnit::kRadians},
    {"grad", CssUnit::kGradians},
    {"ms", CssUnit::kMilliseconds},
    {"s", CssUnit::kSeconds},
    {"hz", CssUnit::kHertz},
    {"khz", CssUnit::kKilohertz},
    {"dpi", CssUnit::kDotsPerInch},
    {"dpcm", CssUnit::kDotsPerCentimeter},
    {"dppx", CssUnit::kDotsPerPixel},
    {"x", CssUnit::kX},
    {"vw", CssUnit::kViewportWidth},
    {"vh", CssUnit::kViewportHeight},
    {"vi", CssUnit::kViewportInlineSize},
    {"vb", CssUnit::kViewportBlockSize},
    {"vmin", CssUnit::kViewportMin},
    {"vmax", CssUnit::kViewportMax},
    {"svw", CssUnit::kSmallViewportWidth},
    {"svh", CssUnit::kSmallViewportHeight},
    {"svi", CssUnit::kSmallViewportInlineSize},
    {"svb", CssUnit::kSmallViewportBlockSize},
    {"svmin", CssUnit::kSmallViewportMin},
    {"svmax", CssUnit::kSmallViewportMax},
    {"lvw", CssUnit::kLargeViewportWidth},
    {"lvh", CssUnit::kLargeViewportHeight},
    {"lvi", CssUnit::kLargeViewportInlineSize},
    {"lvb", CssUnit::kLargeViewportBlockSize},
    {"lvmin", CssUnit::kLargeViewportMin},
    {"lvmax", CssUnit::kLargeViewportMax},
    {"dvw", CssUnit::kDynamicViewportWidth},
    {"dvh", CssUnit::kDynamicViewportHeight},
    {"dvi", CssUnit::kDynamicViewportInlineSize},
    {"dvb", CssUnit::kDynamicViewportBlockSize},
    {"dvmin", CssUnit::kDynamicViewportMin},
    {"dvmax", CssUnit::kDynamicViewportMax},
    {"cqw", CssUnit::kContainerWidth},
    {"cqh", CssUnit::kContainerHeight},
    {"cqi", CssUnit::kContainerInlineSize},
    {"cqb", CssUnit::kContainerBlockSize},
    {"cqmin", CssUnit::kContainerMin},
    {"cqmax", CssUnit::kContainerMax},
    {"rem", CssUnit::kRems},
    {"rex", CssUnit::kRexs},
    {"rch", CssUnit::kRchs},
    {"ric", CssUnit::kRics},
    {"fr", CssUnit::kFlex},
    {"turn", CssUnit::kTurns},
    {"ch", CssUnit::kChs},
    {"ic", CssUnit::kIcs},
    {"lh", CssUnit::kLhs},
    {"rlh", CssUnit::kRlhs},
    {"cap", CssUnit::kCaps},
    {"rcap", CssUnit::kRcaps},
    {"__qem", CssUnit::kQuirkyEms},
});

// Upstream: third_party/blink/renderer/core/css/css_resolution_units.h
constexpr double kCssPixelsPerInch = 96;
constexpr double kCssPixelsPerCentimeter = kCssPixelsPerInch / 2.54;
constexpr double kCssPixelsPerMillimeter = kCssPixelsPerCentimeter / 10;
constexpr double kCssPixelsPerQuarterMillimeter = kCssPixelsPerCentimeter / 40;
constexpr double kCssPixelsPerPoint = kCssPixelsPerInch / 72;
constexpr double kCssPixelsPerPica = kCssPixelsPerInch / 6;

}  // namespace

CssToken::CssToken() = default;
CssToken::CssToken(const CssToken&) = default;
CssToken::CssToken(CssToken&&) = default;
CssToken& CssToken::operator=(const CssToken&) = default;
CssToken& CssToken::operator=(CssToken&&) = default;
CssToken::~CssToken() = default;

// Upstream: third_party/blink/renderer/core/css/parser/css_parser_token.cc
bool CssToken::operator==(const CssToken& other) const {
  if (type != other.type) {
    return false;
  }
  switch (type) {
    case CssTokenType::kDelimiter:
      return delimiter == other.delimiter;
    case CssTokenType::kHash:
      return hash_type == other.hash_type && value == other.value;
    case CssTokenType::kIdent:
    case CssTokenType::kFunction:
    case CssTokenType::kString:
    case CssTokenType::kUrl:
      return value == other.value;
    case CssTokenType::kDimension:
      if (value != other.value) {
        return false;
      }
      [[fallthrough]];
    case CssTokenType::kNumber:
    case CssTokenType::kPercentage:
      return numeric_sign == other.numeric_sign &&
             numeric_value == other.numeric_value &&
             numeric_value_type == other.numeric_value_type;
    case CssTokenType::kUnicodeRange:
      return unicode_range_start == other.unicode_range_start &&
             unicode_range_end == other.unicode_range_end;
    default:
      return true;
  }
}

CssValueId CssToken::Id() const {
  return type == CssTokenType::kIdent ? CachedId() : CssValueId::kInvalid;
}

CssValueId CssToken::FunctionId() const {
  return type == CssTokenType::kFunction ? CachedId() : CssValueId::kInvalid;
}

CssValueId CssToken::CachedId() const {
  if (!id_) {
    id_ = CssValueIdFromName(value);
  }
  return *id_;
}

void SerializeCssToken(const CssToken& token, std::u16string& append_to) {
  switch (token.type) {
    case CssTokenType::kIdent:
      SerializeIdentifier(token.value, append_to);
      return;
    case CssTokenType::kFunction:
      SerializeIdentifier(token.value, append_to);
      append_to.push_back(u'(');
      return;
    case CssTokenType::kAtKeyword:
      append_to.push_back(u'@');
      SerializeIdentifier(token.value, append_to);
      return;
    case CssTokenType::kHash:
      append_to.push_back(u'#');
      SerializeIdentifier(
          token.value, append_to,
          /*skip_start_checks=*/token.hash_type == CssHashType::kUnrestricted);
      return;
    case CssTokenType::kUrl:
      append_to += u"url(";
      SerializeIdentifier(token.value, append_to);
      append_to.push_back(u')');
      return;
    case CssTokenType::kDelimiter:
      if (token.delimiter == '\\') {
        append_to += u"\\\n";
      } else {
        AppendCodePoint(token.delimiter, append_to);
      }
      return;
    case CssTokenType::kNumber:
      if (token.numeric_value_type == CssNumericValueType::kInteger) {
        append_to += base::NumberToString16(
            base::saturated_cast<int64_t>(token.numeric_value));
      } else {
        // A number that no integer was parsed from stays one that no integer
        // is parsed from.
        std::u16string number = ShortestNumberText(token.numeric_value);
        if (number.find_first_of(u".e") == std::u16string::npos) {
          number += u".0";
        }
        append_to += number;
      }
      return;
    case CssTokenType::kPercentage:
      append_to += SixDigitNumberText(token.numeric_value);
      append_to.push_back(u'%');
      return;
    case CssTokenType::kDimension:
      append_to += ShortestNumberText(token.numeric_value);
      SerializeIdentifier(token.value, append_to);
      return;
    case CssTokenType::kUnicodeRange:
      append_to += base::ASCIIToUTF16(base::StringPrintf(
          "U+%X-%X", token.unicode_range_start, token.unicode_range_end));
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
      append_to.push_back(u' ');
      return;
    case CssTokenType::kColon:
      append_to.push_back(u':');
      return;
    case CssTokenType::kSemicolon:
      append_to.push_back(u';');
      return;
    case CssTokenType::kComma:
      append_to.push_back(u',');
      return;
    case CssTokenType::kLeftParenthesis:
      append_to.push_back(u'(');
      return;
    case CssTokenType::kRightParenthesis:
      append_to.push_back(u')');
      return;
    case CssTokenType::kLeftBracket:
      append_to.push_back(u'[');
      return;
    case CssTokenType::kRightBracket:
      append_to.push_back(u']');
      return;
    case CssTokenType::kLeftBrace:
      append_to.push_back(u'{');
      return;
    case CssTokenType::kRightBrace:
      append_to.push_back(u'}');
      return;
    case CssTokenType::kEndOfFile:
    case CssTokenType::kComment:
      NOTREACHED();
  }
}

bool NeedsInsertedComment(const CssToken& a, const CssToken& b) {
  const bool b_is_minus =
      b.type == CssTokenType::kDelimiter && b.delimiter == '-';
  const bool b_is_number = b.type == CssTokenType::kNumber ||
                           b.type == CssTokenType::kPercentage ||
                           b.type == CssTokenType::kDimension;
  const bool b_is_ident_like =
      b.type == CssTokenType::kIdent || b.type == CssTokenType::kFunction ||
      b.type == CssTokenType::kUrl || b.type == CssTokenType::kBadUrl;

  // Rows 1 to 7 of the table.
  if (a.type == CssTokenType::kIdent || a.type == CssTokenType::kAtKeyword ||
      a.type == CssTokenType::kHash || a.type == CssTokenType::kDimension ||
      a.type == CssTokenType::kNumber ||
      (a.type == CssTokenType::kDelimiter &&
       (a.delimiter == '#' || a.delimiter == '-'))) {
    if (a.type == CssTokenType::kIdent &&
        b.type == CssTokenType::kLeftParenthesis) {
      return true;
    }
    if (a.type == CssTokenType::kNumber && b.type == CssTokenType::kDelimiter) {
      if (b.delimiter == '-') {
        return false;
      }
      if (b.delimiter == '%') {
        return true;
      }
    }
    return b_is_ident_like || b_is_number || b.type == CssTokenType::kCdc ||
           b_is_minus;
  }

  // Row 8.
  if (a.type == CssTokenType::kDelimiter && a.delimiter == '@') {
    return b_is_ident_like || b.type == CssTokenType::kCdc || b_is_minus;
  }

  // Rows 9 and 10.
  if (a.type == CssTokenType::kDelimiter &&
      (a.delimiter == '.' || a.delimiter == '+')) {
    return b_is_number;
  }

  // The last row.
  return a.type == CssTokenType::kDelimiter &&
         b.type == CssTokenType::kDelimiter && a.delimiter == '/' &&
         b.delimiter == '*';
}

// Upstream: third_party/blink/renderer/core/css/css_primitive_value.cc
CssUnit CssUnitFromName(std::u16string_view name) {
  for (const UnitName& entry : kUnitNames) {
    if (name.size() != entry.name.size()) {
      continue;
    }
    bool equal = true;
    for (size_t i = 0; i < name.size(); ++i) {
      if (base::ToLowerASCII(name[i]) != entry.name[i]) {
        equal = false;
        break;
      }
    }
    if (equal) {
      return entry.unit;
    }
  }
  return CssUnit::kUnknown;
}

std::string_view CssUnitName(CssUnit unit) {
  switch (unit) {
    case CssUnit::kUnknown:
    case CssUnit::kNumber:
    case CssUnit::kInteger:
      return "";
    case CssUnit::kPercentage:
      return "%";
    case CssUnit::kQuirkyEms:
      return "em";
    default:
      break;
  }
  for (const UnitName& entry : kUnitNames) {
    if (entry.unit == unit) {
      return entry.name;
    }
  }
  return "";
}

// Upstream: third_party/blink/renderer/core/css/css_primitive_value.cc
CssUnitCategory CssUnitCategoryOf(CssUnit unit) {
  switch (unit) {
    case CssUnit::kNumber:
    case CssUnit::kInteger:
      return CssUnitCategory::kNumber;
    case CssUnit::kPercentage:
      return CssUnitCategory::kPercent;
    case CssUnit::kPixels:
    case CssUnit::kCentimeters:
    case CssUnit::kMillimeters:
    case CssUnit::kQuarterMillimeters:
    case CssUnit::kInches:
    case CssUnit::kPoints:
    case CssUnit::kPicas:
      return CssUnitCategory::kLength;
    case CssUnit::kMilliseconds:
    case CssUnit::kSeconds:
      return CssUnitCategory::kTime;
    case CssUnit::kDegrees:
    case CssUnit::kRadians:
    case CssUnit::kGradians:
    case CssUnit::kTurns:
      return CssUnitCategory::kAngle;
    case CssUnit::kHertz:
    case CssUnit::kKilohertz:
      return CssUnitCategory::kFrequency;
    case CssUnit::kDotsPerPixel:
    case CssUnit::kX:
    case CssUnit::kDotsPerInch:
    case CssUnit::kDotsPerCentimeter:
      return CssUnitCategory::kResolution;
    default:
      return CssUnitCategory::kOther;
  }
}

CssUnit CanonicalUnitFor(CssUnitCategory category) {
  switch (category) {
    case CssUnitCategory::kNumber:
      return CssUnit::kNumber;
    case CssUnitCategory::kLength:
      return CssUnit::kPixels;
    case CssUnitCategory::kTime:
      return CssUnit::kSeconds;
    case CssUnitCategory::kAngle:
      return CssUnit::kDegrees;
    case CssUnitCategory::kFrequency:
      return CssUnit::kHertz;
    case CssUnitCategory::kResolution:
      return CssUnit::kDotsPerPixel;
    case CssUnitCategory::kPercent:
    case CssUnitCategory::kOther:
      return CssUnit::kUnknown;
  }
  return CssUnit::kUnknown;
}

double ConversionToCanonicalUnits(CssUnit unit) {
  switch (unit) {
    case CssUnit::kMilliseconds:
      return 0.001;
    case CssUnit::kCentimeters:
      return kCssPixelsPerCentimeter;
    case CssUnit::kDotsPerCentimeter:
      return 1 / kCssPixelsPerCentimeter;
    case CssUnit::kMillimeters:
      return kCssPixelsPerMillimeter;
    case CssUnit::kQuarterMillimeters:
      return kCssPixelsPerQuarterMillimeter;
    case CssUnit::kInches:
      return kCssPixelsPerInch;
    case CssUnit::kDotsPerInch:
      return 1 / kCssPixelsPerInch;
    case CssUnit::kPoints:
      return kCssPixelsPerPoint;
    case CssUnit::kPicas:
      return kCssPixelsPerPica;
    case CssUnit::kRadians:
      return 180 / std::numbers::pi;
    case CssUnit::kGradians:
      return 0.9;
    case CssUnit::kTurns:
      return 360;
    case CssUnit::kKilohertz:
      return 1000;
    default:
      return 1;
  }
}

bool IsLengthUnit(CssUnit unit) {
  return CssUnitCategoryOf(unit) == CssUnitCategory::kLength ||
         IsRelativeLengthUnit(unit);
}

bool IsRelativeLengthUnit(CssUnit unit) {
  switch (unit) {
    case CssUnit::kEms:
    case CssUnit::kExs:
    case CssUnit::kRems:
    case CssUnit::kChs:
    case CssUnit::kRexs:
    case CssUnit::kRchs:
    case CssUnit::kRics:
    case CssUnit::kIcs:
    case CssUnit::kLhs:
    case CssUnit::kRlhs:
    case CssUnit::kCaps:
    case CssUnit::kRcaps:
    case CssUnit::kQuirkyEms:
    case CssUnit::kViewportWidth:
    case CssUnit::kViewportHeight:
    case CssUnit::kViewportInlineSize:
    case CssUnit::kViewportBlockSize:
    case CssUnit::kViewportMin:
    case CssUnit::kViewportMax:
    case CssUnit::kSmallViewportWidth:
    case CssUnit::kSmallViewportHeight:
    case CssUnit::kSmallViewportInlineSize:
    case CssUnit::kSmallViewportBlockSize:
    case CssUnit::kSmallViewportMin:
    case CssUnit::kSmallViewportMax:
    case CssUnit::kLargeViewportWidth:
    case CssUnit::kLargeViewportHeight:
    case CssUnit::kLargeViewportInlineSize:
    case CssUnit::kLargeViewportBlockSize:
    case CssUnit::kLargeViewportMin:
    case CssUnit::kLargeViewportMax:
    case CssUnit::kDynamicViewportWidth:
    case CssUnit::kDynamicViewportHeight:
    case CssUnit::kDynamicViewportInlineSize:
    case CssUnit::kDynamicViewportBlockSize:
    case CssUnit::kDynamicViewportMin:
    case CssUnit::kDynamicViewportMax:
    case CssUnit::kContainerWidth:
    case CssUnit::kContainerHeight:
    case CssUnit::kContainerInlineSize:
    case CssUnit::kContainerBlockSize:
    case CssUnit::kContainerMin:
    case CssUnit::kContainerMax:
      return true;
    default:
      return false;
  }
}

bool IsResolutionUnit(CssUnit unit) {
  return CssUnitCategoryOf(unit) == CssUnitCategory::kResolution;
}

}  // namespace mitto
