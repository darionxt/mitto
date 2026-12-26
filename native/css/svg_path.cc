// Copyright (C) 2002, 2003 The Karbon Developers
// Copyright (C) 2006 Alexander Kellett <lypanov@kde.org>
// Copyright (C) 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007, 2009, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 2013 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2010, 2012. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/svg/svg_parser_utilities.cc
// Upstream: third_party/blink/renderer/core/svg/svg_path_data.h
// Upstream: third_party/blink/renderer/core/svg/svg_path_parser.cc
// Upstream: third_party/blink/renderer/core/svg/svg_path_parser.h
// Upstream: third_party/blink/renderer/core/svg/svg_path_string_builder.cc
// Upstream: third_party/blink/renderer/core/svg/svg_path_string_source.cc
// Upstream: third_party/blink/renderer/core/svg/svg_path_utilities.cc

#include "mitto/css/svg_path.h"

#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

namespace {

bool IsHTMLSpace(char16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}

bool IsDigit(char16_t c) {
  return c >= '0' && c <= '9';
}

bool IsValidRange(float value) {
  constexpr float kMax = std::numeric_limits<float>::max();
  return value >= -kMax && value <= kMax;
}

constexpr auto kCommandLetters = std::to_array<char16_t>(
    {0,    u'Z', u'M', u'm', u'L', u'l', u'C', u'c', u'Q', u'q',
     u'A', u'a', u'H', u'h', u'V', u'v', u'S', u's', u'T', u't'});

SvgPathCommand CommandOf(char16_t letter) {
  if (letter == u'z') {
    return SvgPathCommand::kClosePath;
  }
  for (size_t i = 1; i < kCommandLetters.size(); ++i) {
    if (kCommandLetters[i] == letter) {
      return static_cast<SvgPathCommand>(i);
    }
  }
  return SvgPathCommand::kUnknown;
}

// Reads path data, one segment at a time.
class SvgPathReader {
 public:
  explicit SvgPathReader(std::u16string_view data) : rest_(data) {
    SkipSvgSpaces(rest_);
  }
  SvgPathReader(const SvgPathReader&) = delete;
  SvgPathReader& operator=(const SvgPathReader&) = delete;

  bool HasMoreData() const { return !rest_.empty(); }
  // Nullopt for an error.
  std::optional<SvgPathSegment> ReadSegment();

 private:
  // The next command, which its letter or, after another one, a number starts.
  SvgPathCommand ReadCommand();

  // Each of these does nothing after an error.
  void ReadNumber(float& number);
  void ReadPoint(SvgPathPoint& point);
  // "0" or "1", which no space or comma has to follow.
  void ReadArcFlag(bool& flag);

  std::u16string_view rest_;
  SvgPathCommand previous_command_ = SvgPathCommand::kUnknown;
  bool has_error_ = false;
};

SvgPathCommand SvgPathReader::ReadCommand() {
  const char16_t next = rest_.front();
  const SvgPathCommand command = CommandOf(next);
  if (previous_command_ == SvgPathCommand::kUnknown &&
      command != SvgPathCommand::kMoveToAbs &&
      command != SvgPathCommand::kMoveToRel) {
    return SvgPathCommand::kUnknown;
  }
  if (command != SvgPathCommand::kUnknown) {
    rest_.remove_prefix(1);
    return command;
  }
  // Numbers after a command's are those of another such command, and after a
  // move's those of a line. What closes a path takes none.
  if ((!IsDigit(next) && next != u'+' && next != u'-' && next != u'.') ||
      previous_command_ == SvgPathCommand::kClosePath) {
    return SvgPathCommand::kUnknown;
  }
  switch (previous_command_) {
    case SvgPathCommand::kMoveToAbs:
      return SvgPathCommand::kLineToAbs;
    case SvgPathCommand::kMoveToRel:
      return SvgPathCommand::kLineToRel;
    default:
      return previous_command_;
  }
}

void SvgPathReader::ReadNumber(float& number) {
  has_error_ = has_error_ || !ParseSvgNumber(rest_, number);
}

void SvgPathReader::ReadPoint(SvgPathPoint& point) {
  ReadNumber(point.x);
  ReadNumber(point.y);
}

void SvgPathReader::ReadArcFlag(bool& flag) {
  if (has_error_ || rest_.empty() ||
      (rest_.front() != u'0' && rest_.front() != u'1')) {
    has_error_ = true;
    return;
  }
  flag = rest_.front() == u'1';
  rest_.remove_prefix(1);
  SkipSvgSpacesOrComma(rest_);
}

std::optional<SvgPathSegment> SvgPathReader::ReadSegment() {
  SvgPathSegment segment;
  segment.command = previous_command_ = ReadCommand();
  switch (segment.command) {
    case SvgPathCommand::kUnknown:
      return std::nullopt;
    case SvgPathCommand::kClosePath:
      SkipSvgSpaces(rest_);
      break;
    case SvgPathCommand::kCurveToCubicAbs:
    case SvgPathCommand::kCurveToCubicRel:
      ReadPoint(segment.point1);
      [[fallthrough]];
    case SvgPathCommand::kCurveToCubicSmoothAbs:
    case SvgPathCommand::kCurveToCubicSmoothRel:
      ReadPoint(segment.point2);
      [[fallthrough]];
    case SvgPathCommand::kMoveToAbs:
    case SvgPathCommand::kMoveToRel:
    case SvgPathCommand::kLineToAbs:
    case SvgPathCommand::kLineToRel:
    case SvgPathCommand::kCurveToQuadraticSmoothAbs:
    case SvgPathCommand::kCurveToQuadraticSmoothRel:
      ReadPoint(segment.target);
      break;
    case SvgPathCommand::kLineToHorizontalAbs:
    case SvgPathCommand::kLineToHorizontalRel:
      ReadNumber(segment.target.x);
      break;
    case SvgPathCommand::kLineToVerticalAbs:
    case SvgPathCommand::kLineToVerticalRel:
      ReadNumber(segment.target.y);
      break;
    case SvgPathCommand::kCurveToQuadraticAbs:
    case SvgPathCommand::kCurveToQuadraticRel:
      ReadPoint(segment.point1);
      ReadPoint(segment.target);
      break;
    case SvgPathCommand::kArcAbs:
    case SvgPathCommand::kArcRel:
      ReadPoint(segment.point1);
      ReadNumber(segment.point2.x);
      ReadArcFlag(segment.arc_large);
      ReadArcFlag(segment.arc_sweep);
      ReadPoint(segment.target);
      break;
  }
  if (has_error_) {
    return std::nullopt;
  }
  return segment;
}

void AppendNumber(float number, std::u16string& result) {
  result += u' ';
  result += SixDigitNumberText(number);
}

void AppendPoint(const SvgPathPoint& point, std::u16string& result) {
  AppendNumber(point.x, result);
  AppendNumber(point.y, result);
}

void AppendFlag(bool flag, std::u16string& result) {
  result += flag ? u" 1" : u" 0";
}

void AppendSegment(const SvgPathSegment& segment, std::u16string& result) {
  result += kCommandLetters[static_cast<size_t>(segment.command)];
  switch (segment.command) {
    case SvgPathCommand::kUnknown:
      NOTREACHED();
    case SvgPathCommand::kClosePath:
      break;
    case SvgPathCommand::kMoveToAbs:
    case SvgPathCommand::kMoveToRel:
    case SvgPathCommand::kLineToAbs:
    case SvgPathCommand::kLineToRel:
    case SvgPathCommand::kCurveToQuadraticSmoothAbs:
    case SvgPathCommand::kCurveToQuadraticSmoothRel:
      AppendPoint(segment.target, result);
      break;
    case SvgPathCommand::kLineToHorizontalAbs:
    case SvgPathCommand::kLineToHorizontalRel:
      AppendNumber(segment.target.x, result);
      break;
    case SvgPathCommand::kLineToVerticalAbs:
    case SvgPathCommand::kLineToVerticalRel:
      AppendNumber(segment.target.y, result);
      break;
    case SvgPathCommand::kCurveToCubicAbs:
    case SvgPathCommand::kCurveToCubicRel:
      AppendPoint(segment.point1, result);
      AppendPoint(segment.point2, result);
      AppendPoint(segment.target, result);
      break;
    case SvgPathCommand::kCurveToCubicSmoothAbs:
    case SvgPathCommand::kCurveToCubicSmoothRel:
      AppendPoint(segment.point2, result);
      AppendPoint(segment.target, result);
      break;
    case SvgPathCommand::kCurveToQuadraticAbs:
    case SvgPathCommand::kCurveToQuadraticRel:
      AppendPoint(segment.point1, result);
      AppendPoint(segment.target, result);
      break;
    case SvgPathCommand::kArcAbs:
    case SvgPathCommand::kArcRel:
      AppendPoint(segment.point1, result);
      AppendNumber(segment.point2.x, result);
      AppendFlag(segment.arc_large, result);
      AppendFlag(segment.arc_sweep, result);
      AppendPoint(segment.target, result);
      break;
  }
}

// The segments before the first error.
SvgPath ParsePath(std::u16string_view data, bool& has_error) {
  SvgPath path;
  SvgPathReader reader(data);
  while (reader.HasMoreData()) {
    const std::optional<SvgPathSegment> segment = reader.ReadSegment();
    if (!segment) {
      has_error = true;
      break;
    }
    path.push_back(*segment);
  }
  return path;
}

}  // namespace

void SkipSvgSpaces(std::u16string_view& value) {
  while (!value.empty() && IsHTMLSpace(value.front())) {
    value.remove_prefix(1);
  }
}

void SkipSvgSpacesOrComma(std::u16string_view& value) {
  if (!value.empty() && !IsHTMLSpace(value.front()) && value.front() != ',') {
    return;
  }
  SkipSvgSpaces(value);
  if (!value.empty() && value.front() == ',') {
    value.remove_prefix(1);
    SkipSvgSpaces(value);
  }
}

bool ParseSvgNumber(std::u16string_view& value, float& number, int mode) {
  if (mode & kAllowLeadingWhitespace) {
    SkipSvgSpaces(value);
  }
  std::u16string_view rest = value;
  int sign = 1;
  if (!rest.empty() && rest.front() == '+') {
    rest.remove_prefix(1);
  } else if (!rest.empty() && rest.front() == '-') {
    rest.remove_prefix(1);
    sign = -1;
  }
  if (rest.empty() || (!IsDigit(rest.front()) && rest.front() != '.')) {
    return false;
  }
  size_t digits_count = 0;
  while (digits_count < rest.size() && IsDigit(rest[digits_count])) {
    ++digits_count;
  }
  float integer = 0;
  if (digits_count != 0) {
    float multiplier = 1;
    for (size_t index = digits_count; index > 0; --index) {
      integer += multiplier * static_cast<float>(rest[index - 1] - '0');
      multiplier *= 10;
    }
    if (!IsValidRange(integer)) {
      return false;
    }
    rest.remove_prefix(digits_count);
  }
  float decimal = 0;
  if (!rest.empty() && rest.front() == '.') {
    rest.remove_prefix(1);
    // A digit must follow the point.
    if (rest.empty() || !IsDigit(rest.front())) {
      return false;
    }
    float fraction = 1;
    size_t decimal_count = 0;
    while (decimal_count < rest.size() && IsDigit(rest[decimal_count])) {
      fraction *= static_cast<float>(0.1);
      decimal += (rest[decimal_count] - '0') * fraction;
      ++decimal_count;
    }
    rest.remove_prefix(decimal_count);
  }
  number = integer + decimal;
  number *= sign;
  // An exponent, but not the start of a unit such as ex or em.
  if (rest.size() > 1 && (rest[0] == 'e' || rest[0] == 'E') && rest[1] != 'x' &&
      rest[1] != 'm') {
    rest.remove_prefix(1);
    bool exponent_is_negative = false;
    if (rest.front() == '+') {
      rest.remove_prefix(1);
    } else if (rest.front() == '-') {
      rest.remove_prefix(1);
      exponent_is_negative = true;
    }
    if (rest.empty() || !IsDigit(rest.front())) {
      return false;
    }
    float exponent = 0;
    size_t exponent_count = 0;
    while (exponent_count < rest.size() && IsDigit(rest[exponent_count])) {
      exponent *= static_cast<float>(10);
      exponent += rest[exponent_count] - '0';
      ++exponent_count;
    }
    if (exponent_is_negative) {
      exponent = -exponent;
    }
    if (exponent > std::numeric_limits<float>::max_exponent10) {
      return false;
    }
    if (exponent) {
      number *= static_cast<float>(std::pow(10.0, exponent));
    }
    rest.remove_prefix(exponent_count);
  }
  if (!IsValidRange(number)) {
    return false;
  }
  value = rest;
  if (mode & kAllowTrailingWhitespace) {
    SkipSvgSpacesOrComma(value);
  }
  return true;
}

std::optional<SvgPath> ParseSvgPath(std::u16string_view data) {
  bool has_error = false;
  SvgPath path = ParsePath(data, has_error);
  if (has_error) {
    return std::nullopt;
  }
  return path;
}

SvgPath ParseSvgPathUntilError(std::u16string_view data) {
  bool has_error = false;
  return ParsePath(data, has_error);
}

// SVGPathAbsolutizer.
bool IsRelative(SvgPathCommand command) {
  return command >= SvgPathCommand::kMoveToAbs &&
         std::to_underlying(command) % 2 == 1;
}

SvgPathCommand AbsoluteCommand(SvgPathCommand command) {
  return IsRelative(command)
             ? static_cast<SvgPathCommand>(std::to_underlying(command) - 1)
             : command;
}

bool IsOneAxis(SvgPathCommand command) {
  const SvgPathCommand absolute = AbsoluteCommand(command);
  return absolute == SvgPathCommand::kLineToHorizontalAbs ||
         absolute == SvgPathCommand::kLineToVerticalAbs;
}

SvgPath AbsoluteSvgPath(const SvgPath& path) {
  SvgPath result = path;
  SvgPathPoint current;
  SvgPathPoint sub_path;
  const auto add_current = [&](SvgPathPoint& point) {
    point.x += current.x;
    point.y += current.y;
  };
  for (SvgPathSegment& segment : result) {
    if (IsRelative(segment.command)) {
      segment.command = AbsoluteCommand(segment.command);
      if (segment.command != SvgPathCommand::kArcAbs) {
        add_current(segment.point1);
        add_current(segment.point2);
      }
      add_current(segment.target);
    }
    switch (segment.command) {
      case SvgPathCommand::kClosePath:
        current = sub_path;
        break;
      case SvgPathCommand::kLineToHorizontalAbs:
        current.x = segment.target.x;
        break;
      case SvgPathCommand::kLineToVerticalAbs:
        current.y = segment.target.y;
        break;
      case SvgPathCommand::kMoveToAbs:
        current = sub_path = segment.target;
        break;
      default:
        current = segment.target;
        break;
    }
  }
  return result;
}

std::u16string SvgPathText(const SvgPath& path) {
  std::u16string result;
  for (const SvgPathSegment& segment : path) {
    if (!result.empty()) {
      result += u' ';
    }
    AppendSegment(segment, result);
  }
  return result;
}

}  // namespace mitto
